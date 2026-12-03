from docx import Document
from docx.shared import Inches,Pt,RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.enum.table import WD_TABLE_ALIGNMENT,WD_CELL_VERTICAL_ALIGNMENT
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from pathlib import Path
p=Path('review-report/SafeAPI_Project_Review_3.docx'); d=Document(p)
# Replace the cover content before its page break with a polished title, student list and register numbers.
body=d._element.body
children=list(body)
# identify initial table and remove it (cover has only this table)
for tbl in d.tables:
    tbl._element.getparent().remove(tbl._element)
# remove initial paragraphs until first page break; recreate minimal cover.
for child in list(body):
    if child.tag==qn('w:sectPr'): continue
    body.remove(child)
    if child.tag==qn('w:p'):
        br=child.xpath('.//w:br[@w:type="page"]')
        if br: break
# Construct cover with deliberate whitespace and centered hierarchy.
sp=d.add_paragraph(); sp.alignment=WD_ALIGN_PARAGRAPH.CENTER; sp.paragraph_format.space_before=Pt(54); sp.paragraph_format.space_after=Pt(16)
r=sp.add_run('PROJECT REVIEW 3'); r.bold=True; r.font.size=Pt(13); r.font.color.rgb=RGBColor(28,91,72)
t=d.add_paragraph(style='Title'); t.alignment=WD_ALIGN_PARAGRAPH.CENTER; t.paragraph_format.space_before=Pt(30); t.paragraph_format.space_after=Pt(10); t.add_run('SafeAPI')
st=d.add_paragraph(); st.alignment=WD_ALIGN_PARAGRAPH.CENTER; st.paragraph_format.left_indent=Inches(.7); st.paragraph_format.right_indent=Inches(.7); st.paragraph_format.space_after=Pt(35)
r=st.add_run('A Domain-Specific Language and Compiler for Secure API Policy Enforcement'); r.font.size=Pt(15); r.font.color.rgb=RGBColor(55,68,64)
cap=d.add_paragraph(); cap.alignment=WD_ALIGN_PARAGRAPH.CENTER; cap.paragraph_format.space_after=Pt(14); rr=cap.add_run('PROJECT TEAM'); rr.bold=True; rr.font.size=Pt(10); rr.font.color.rgb=RGBColor(28,91,72)
tab=d.add_table(rows=1,cols=2); tab.alignment=WD_TABLE_ALIGNMENT.CENTER; tab.style='Light Shading Accent 1'; tab.autofit=False; tab.columns[0].width=Inches(3.5); tab.columns[1].width=Inches(1.7)
for c,txt in zip(tab.rows[0].cells,['Student name','Register number']): c.text=txt
for name,num in [('Kushal Bhogi','24BCE0909'),('K Theja Reddy','24BCE0952'),('PINJARI Ganesh','24BCE2570')]:
 cells=tab.add_row().cells; cells[0].text=name; cells[1].text=num
for row in tab.rows:
 for cell in row.cells: cell.vertical_alignment=WD_CELL_VERTICAL_ALIGNMENT.CENTER
info=d.add_paragraph(); info.alignment=WD_ALIGN_PARAGRAPH.CENTER; info.paragraph_format.space_before=Pt(34); info.paragraph_format.space_after=Pt(5); rr=info.add_run('Department  •  Programme / Branch  •  College'); rr.bold=True; rr.font.size=Pt(10)
info2=d.add_paragraph(); info2.alignment=WD_ALIGN_PARAGRAPH.CENTER; info2.paragraph_format.space_after=Pt(4); info2.add_run('[Complete institutional details]')
info3=d.add_paragraph(); info3.alignment=WD_ALIGN_PARAGRAPH.CENTER; info3.add_run('Project Guide: [Enter name]     |     Academic Year: [Enter year]')
info4=d.add_paragraph(); info4.alignment=WD_ALIGN_PARAGRAPH.CENTER; info4.add_run('Review Date: [Enter date]')
end=d.add_paragraph(); end.add_run().add_break()
end.runs[0]._element.get_or_add_rPr()
br=OxmlElement('w:br'); br.set(qn('w:type'),'page'); end.runs[0]._r.append(br)
# Add top-level cover accent via small label color only; leave remainder report untouched.
d.save(p); print(p.resolve())
